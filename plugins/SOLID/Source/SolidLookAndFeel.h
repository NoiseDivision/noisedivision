#pragma once
// SOLID's look: cream enamel, black print that stands slightly off the panel with a gloss, 3D knobs with
// knurled skirts and domed black caps, square backlit switches, a glowing meter.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace sc
{
const juce::Colour ink { 0xff2a2520 }, inkSoft { 0xff5c5246 }, red { 0xffa8291c }, cream { 0xfff7f1e4 }, creamDark { 0xffd9ceb6 },
                   edge { 0xffa99c82 }, vfd { 0xffffd9a0 }, vfdDim { 0xffb38a57 }, amber { 0xffffb547 };
inline juce::Image img (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
}

class SolidLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SolidLookAndFeel()
    {
        w500 = juce::Typeface::createSystemTypefaceFor (BinaryData::Jost500_ttf, BinaryData::Jost500_ttfSize);
        w600 = juce::Typeface::createSystemTypefaceFor (BinaryData::Jost600_ttf, BinaryData::Jost600_ttfSize);
        w700 = juce::Typeface::createSystemTypefaceFor (BinaryData::Jost700_ttf, BinaryData::Jost700_ttfSize);
        vt = juce::Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf, BinaryData::VT323Regular_ttfSize);
        knob = sc::img (BinaryData::knob_png, BinaryData::knob_pngSize);
        pointer = sc::img (BinaryData::pointer_png, BinaryData::pointer_pngSize);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xfff4ede0));
        setColour (juce::PopupMenu::textColourId, sc::ink);
        setColour (juce::PopupMenu::headerTextColourId, sc::red);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2a2420));
        setColour (juce::PopupMenu::highlightedTextColourId, sc::vfd);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf81e1814));
        setColour (juce::TooltipWindow::textColourId, juce::Colour (0xfff2e8d6));
        setColour (juce::TooltipWindow::outlineColourId, sc::amber.withAlpha (0.5f));
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xfff4ede0));
        setColour (juce::AlertWindow::textColourId, sc::ink);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff17110d));
        setColour (juce::TextEditor::textColourId, sc::vfd);
        setColour (juce::TextEditor::outlineColourId, sc::edge);
        setColour (juce::TextEditor::focusedOutlineColourId, sc::red);
        setColour (juce::TextButton::buttonColourId, sc::creamDark);
        setColour (juce::TextButton::textColourOffId, sc::ink);
    }

    juce::Font font (float h, int weight = 600) const
    { return juce::Font (juce::FontOptions (weight >= 700 ? w700 : (weight >= 600 ? w600 : w500)).withHeight (h)); }
    juce::Font display (float h) const { return juce::Font (juce::FontOptions (vt).withHeight (h)); }

    // printed text that stands a little off the panel, glossy: a soft shadow below, a light edge above,
    // a gradient from a sheen at the top to deep ink
    static void raised (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                        juce::Justification j = juce::Justification::centred, float tracking = 0.18f,
                        juce::Colour top = juce::Colour (0xff8a8077), juce::Colour mid = juce::Colour (0xff3a332c), juce::Colour low = juce::Colour (0xff15110e),
                        float shadow = 1.0f)
    {
        juce::GlyphArrangement ga;
        const auto ft = f.withExtraKerningFactor (tracking);
        ga.addFittedText (ft, t, r.getX(), r.getY(), r.getWidth(), r.getHeight(), j, 1, 1.0f);
        juce::Path p; ga.createPath (p);
        const auto b = p.getBounds();
        const float hgt = ft.getHeight();
        const float o1 = juce::jmin (1.4f, hgt * 0.05f) + 0.4f, o2 = juce::jmin (2.6f, hgt * 0.09f) + 0.6f;
        g.setColour (juce::Colour (0x4a3c2814).withMultipliedAlpha (shadow)); g.fillPath (p, juce::AffineTransform::translation (0, o1));
        g.setColour (juce::Colour (0x1e3c2814).withMultipliedAlpha (shadow)); g.fillPath (p, juce::AffineTransform::translation (0.3f, o2));
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillPath (p, juce::AffineTransform::translation (0, -0.6f));
        juce::ColourGradient grad (top, 0, b.getY(), low, 0, b.getBottom(), false);
        grad.addColour (0.34, mid); grad.addColour (0.64, low); grad.addColour (1.0, low.interpolatedWith (mid, 0.5f));
        g.setGradientFill (grad); g.fillPath (p);
    }
    static void raisedRed (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                           juce::Justification j = juce::Justification::centred, float tracking = 0.02f)
    { raised (g, t, r, f, j, tracking, juce::Colour (0xfff39080), juce::Colour (0xffc2341f), juce::Colour (0xff86190e), 0.45f); }
    static void raisedSoft (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                            juce::Justification j = juce::Justification::centredLeft, float tracking = 0.3f)
    { raised (g, t, r, f, j, tracking, juce::Colour (0xffa89a88), juce::Colour (0xff5c5246), juce::Colour (0xff3a322a), 0.8f); }

    // a raised cream button face
    static void creamButton (juce::Graphics& g, juce::Rectangle<float> r, bool over, bool down)
    {
        g.setColour (juce::Colour (0xffb3a68b)); g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 2.0f), 6);
        juce::ColourGradient grad (juce::Colour (down ? 0xffe5dccb : (over ? 0xfffbf6ec : 0xfff7f1e4)), 0, r.getY(),
                                   juce::Colour (down ? 0xffd0c4ab : 0xffd9ceb6), 0, r.getBottom(), false);
        g.setGradientFill (grad); g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 0.0f), 6);
        g.setColour (sc::edge); g.drawRoundedRectangle (r.translated (0, down ? 1.0f : 0.0f).reduced (0.5f), 6, 1);
    }
    // a dark glowing window (VFD)
    static void vfdWindow (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillRoundedRectangle (r.translated (0, 1), 6);
        juce::ColourGradient grad (juce::Colour (0xff120d0a), 0, r.getY(), juce::Colour (0xff1e1712), 0, r.getBottom(), false);
        g.setGradientFill (grad); g.fillRoundedRectangle (r, 6);
        for (int i = 0; i < 4; ++i)
        { g.setColour (juce::Colours::black.withAlpha (0.35f - 0.08f * (float) i)); g.drawHorizontalLine ((int) r.getY() + 1 + i, r.getX() + 4, r.getRight() - 4); }
    }
    static void glowText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                          juce::Justification j, juce::Colour c = sc::vfd)
    {
        g.setFont (f);
        g.setColour (c.withAlpha (0.18f));
        for (auto d : { juce::Point<float> (-1, 0), juce::Point<float> (1, 0), juce::Point<float> (0, -1), juce::Point<float> (0, 1) })
            g.drawText (t, r.translated (d.x, d.y), j, false);
        g.setColour (c); g.drawText (t, r, j, false);
    }
    // light spilling from a lit button onto the panel: a soft blur that follows the button's rounded shape
    static void glow (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour c, float strength, int radius)
    {
        juce::Path p; p.addRoundedRectangle (r, corner);
        juce::DropShadow (c.withAlpha (strength), radius, {}).drawForPath (g, p);
        juce::DropShadow (c.brighter (0.4f).withAlpha (strength * 0.5f), radius / 3, {}).drawForPath (g, p);
    }
    // a square backlit switch: lit amber glass, or an unlit cream key
    static void squareSwitch (juce::Graphics& g, juce::Rectangle<float> r, bool lit, bool down, juce::Colour litColour = juce::Colour (0xffe8913d))
    {
        if (lit)
        {
            // (the glow on the panel around it is painted by the panel, so it isn't cut off at the button's edge)
            g.setColour (juce::Colour (0x66503414)); g.fillRoundedRectangle (r.translated (0, 3), 8);
            juce::ColourGradient grad (juce::Colour (0xfffff6e2), r.getCentreX(), r.getCentreY() - r.getHeight() * 0.05f,
                                       litColour.darker (0.45f), r.getRight(), r.getBottom(), true);
            grad.addColour (0.35, litColour.brighter (0.6f)); grad.addColour (0.75, litColour);
            g.setGradientFill (grad); g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 0.0f), 8);
        }
        else
        {
            g.setColour (juce::Colour (0xffa99c82)); g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 3.0f), 8);
            g.setColour (juce::Colour (0x40503414)); g.fillRoundedRectangle (r.translated (0, 6).expanded (1), 9);
            juce::ColourGradient grad (juce::Colour (0xfff6f0e3), 0, r.getY(), juce::Colour (0xffd6cab1), 0, r.getBottom(), false);
            g.setGradientFill (grad); g.fillRoundedRectangle (r.translated (0, down ? 2.0f : 0.0f), 8);
        }
        g.setColour (juce::Colour (0xff8f826b)); g.drawRoundedRectangle (r.translated (0, (down ? (lit ? 1.0f : 2.0f) : 0.0f)).reduced (0.5f), 8, 1);
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.6f : 0.9f));
        g.drawHorizontalLine ((int) r.getY() + 2 + (down ? 1 : 0), r.getX() + 6, r.getRight() - 6);
    }

    // knobs: the scale's dots and numbers printed around it, the rendered knob, the pointer turned
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto box = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float d = (float) s.getProperties().getWithDefault ("d", 88.0);
        const auto c = juce::Point<float> (box.getCentreX(), box.getY() + 79.0f);
        const float ang = a0 + pos * (a1 - a0);
        const auto steps = juce::StringArray::fromTokens (s.getProperties()["steps"].toString(), "|", "");
        const auto ends = juce::StringArray::fromTokens (s.getProperties()["ends"].toString(), "|", "");
        const float R = d * 0.5f + 11.0f, Rn = d * 0.5f + 27.0f;
        auto at = [&] (float a, float r) { return juce::Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };
        const int nd = steps.size() > 1 ? steps.size() : 11;
        for (int i = 0; i < nd; ++i)
        {
            const auto p = at (a0 + (a1 - a0) * (float) i / (float) (nd - 1), R);
            g.setColour (juce::Colour (0x733c2814)); g.fillEllipse (p.x - 2, p.y - 1.2f, 4, 4);
            juce::ColourGradient dot (juce::Colour (0xff8a8077), p.x - 1, p.y - 1.5f, juce::Colour (0xff100d0b), p.x + 1.5f, p.y + 2, true);
            g.setGradientFill (dot); g.fillEllipse (p.x - 2, p.y - 2, 4, 4);
        }
        auto label = [&] (const juce::String& t, float a)
        {
            const auto p = at (a, Rn);
            raised (g, t, juce::Rectangle<float> (p.x - 24, p.y - 9, 48, 18), font (13.0f, 600), juce::Justification::centred, 0.0f);
        };
        if (steps.size() > 1) for (int i = 0; i < steps.size(); ++i) label (steps[i], a0 + (a1 - a0) * (float) i / (float) (steps.size() - 1));
        else if (ends.size() == 2) { label (ends[0], a0); label (ends[1], a1); }
        const float ks = d * 1.15f;            // the image has a margin for the shadow
        const auto kr = juce::Rectangle<float> (ks, ks).withCentre (c);
        g.setOpacity (1.0f);
        g.drawImage (knob, kr, juce::RectanglePlacement::stretchToFit);
        g.drawImageTransformed (pointer, juce::AffineTransform::scale (ks / (float) pointer.getWidth())
                                             .translated (-ks * 0.5f, -ks * 0.5f).rotated (ang).translated (c.x, c.y));
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto kind = b.getProperties()["kind"].toString();
        const auto r = b.getLocalBounds().toFloat();
        if (kind == "square") squareSwitch (g, r.reduced (6), b.getToggleState(), down);
        else if (kind == "seg")
        {
            const bool on = b.getToggleState();
            juce::ColourGradient grad (juce::Colour (on ? 0xff3a322c : 0xfff7f1e4), 0, r.getY(), juce::Colour (on ? 0xff1a1512 : 0xffd9ceb6), 0, r.getBottom(), false);
            g.setGradientFill (grad); g.fillRect (r);
            g.setColour (juce::Colour (0xffb9ad95)); g.drawVerticalLine ((int) r.getRight() - 1, r.getY(), r.getBottom());
        }
        else if (kind == "in")
        {
            const bool on = b.getToggleState(); const auto q = r.reduced (8);
            g.setColour (juce::Colour (0x73501e0a)); g.fillRoundedRectangle (q.translated (0, 4), 10);
            juce::ColourGradient grad (on ? juce::Colour (0xfffff1dc) : juce::Colour (0xffd8b3a6), q.getCentreX(), q.getCentreY() - 4,
                                       on ? juce::Colour (0xff9d2416) : juce::Colour (0xff5e241c), q.getRight(), q.getBottom(), true);
            grad.addColour (0.3, on ? juce::Colour (0xffffb08a) : juce::Colour (0xffb56a5c)); grad.addColour (0.65, on ? juce::Colour (0xffe5523d) : juce::Colour (0xff8a3226));
            g.setGradientFill (grad); g.fillRoundedRectangle (q.translated (0, down ? 1.0f : 0.0f), 10);
            g.setColour (juce::Colour (0xff6d1a10)); g.drawRoundedRectangle (q.reduced (1).translated (0, down ? 1.0f : 0.0f), 10, 2);
        }
        else creamButton (g, r.reduced (1, 2), over, down);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        const auto kind = b.getProperties()["kind"].toString();
        if (kind == "square") return;                         // their labels are printed on the panel
        auto r = b.getLocalBounds().toFloat();
        const float fh = (float) b.getProperties().getWithDefault ("fh", 14.0);
        if (kind == "seg")
        {
            if (b.getToggleState()) glowText (g, b.getButtonText(), r, font (fh, 700).withExtraKerningFactor (0.14f), juce::Justification::centred);
            else raised (g, b.getButtonText(), r, font (fh, 700), juce::Justification::centred, 0.14f);
            return;
        }
        if (kind == "in")
        {
            g.setFont (font (20, 700).withExtraKerningFactor (0.1f));
            g.setColour (b.getToggleState() ? juce::Colour (0xff5e130a) : juce::Colour (0xff2a0d08));
            g.drawText (b.getButtonText(), r.translated (0, down ? 1.0f : 0.0f), juce::Justification::centred, false);
            return;
        }
        const bool lamp = b.getProperties()["lamp"];
        r = r.reduced (1, 2).translated (0, down ? 1.0f : 0.0f);
        if (lamp)
        {
            const auto lr = juce::Rectangle<float> (r.getX() + 10, r.getCentreY() - 5, 10, 10);
            if (b.getToggleState())
            {
                g.setColour (sc::amber.withAlpha (0.35f)); g.fillEllipse (lr.expanded (3));
                juce::ColourGradient lg (juce::Colour (0xfffff1c2), lr.getX() + 3, lr.getY() + 3, juce::Colour (0xffe8913d), lr.getRight(), lr.getBottom(), true);
                g.setGradientFill (lg);
            }
            else g.setColour (juce::Colour (0xff8d8271));
            g.fillEllipse (lr);
            r.removeFromLeft (18);
        }
        if (! b.isEnabled()) g.setOpacity (0.45f);
        raised (g, b.getButtonText(), r, font (fh, 700), juce::Justification::centred, 0.1f);
    }
    juce::Font getPopupMenuFont() override { return font (17.0f, 500); }
    juce::Font getAlertWindowMessageFont() override { return font (17.0f, 500); }
    juce::Font getAlertWindowTitleFont() override { return font (20.0f, 700); }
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
    juce::AttributedString tip (const juce::String& t) const { juce::AttributedString s; s.append (t, font (16.0f, 500), juce::Colour (0xfff2e8d6)); return s; }
    juce::Typeface::Ptr w500, w600, w700, vt;
    juce::Image knob, pointer;
};
