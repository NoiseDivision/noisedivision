#pragma once
// MERGE's look: ACID LAB. Black, concrete greys, one toxic lime; specimens, a reaction chamber, an assay.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace mgc
{
const juce::Colour bg { 0xff0a0a0a }, deep { 0xff050505 }, panel { 0xff141414 }, panel2 { 0xff101010 }, line { 0xff2b2b2b }, line2 { 0xff3a3a3a },
                   text { 0xfff0f0ec }, dim { 0xff9c9c95 }, faint { 0xff77776f }, acid { 0xffc8ff1f }, acidDeep { 0xff1a2208 };
// the layers' greys (1 to 8), light to dark, so the lime compound is the only colour
inline juce::Colour layer (int i)
{
    static const juce::uint32 c[] = { 0xffe6e6e0, 0xffb8b8b0, 0xff8f8f88, 0xffd4d9c4, 0xffa8ada0, 0xffc9c2b5, 0xff9da3a8, 0xff76766f };
    return juce::Colour (c[juce::jlimit (0, 7, i)]);
}
}

class MergeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MergeLookAndFeel()
    {
        bold = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
        medium = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
        monoSemi = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
        using namespace mgc;
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff121212));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, acid);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, acidDeep);
        setColour (juce::PopupMenu::highlightedTextColourId, acid);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf0121212));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, acid.withAlpha (0.6f));
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::textColourOffId, text);
    }

    juce::Font head (float h) const   { return juce::Font (juce::FontOptions (bold).withHeight (h)); }
    juce::Font headMed (float h) const { return juce::Font (juce::FontOptions (medium).withHeight (h)); }
    juce::Font lab (float h) const    { return juce::Font (juce::FontOptions (mono).withHeight (h)); }
    juce::Font labSemi (float h) const { return juce::Font (juce::FontOptions (monoSemi).withHeight (h)); }

    static juce::Path arc (juce::Point<float> c, float r, float a0, float a1)
    { juce::Path p; p.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true); return p; }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        using namespace mgc;
        const auto box = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float size = std::min (box.getWidth(), box.getHeight()), r = size * 0.4f, sw = size * 0.072f;
        const auto c = box.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        g.setColour (line); g.strokePath (arc (c, r, a0, a1), juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (pos > 0.003f)
        {
            g.setColour (acid.withAlpha (0.18f)); g.strokePath (arc (c, r, a0, ang), juce::PathStrokeType (sw * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (acid); g.strokePath (arc (c, r, a0, ang), juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float rc = size * 0.27f;
        g.setColour (juce::Colour (0xff1a1a1a)); g.fillEllipse (juce::Rectangle<float> (rc * 2, rc * 2).withCentre (c));
        g.setColour (line2); g.drawEllipse (juce::Rectangle<float> (rc * 2, rc * 2).withCentre (c), 1.0f);
        juce::Path p; p.startNewSubPath (c); p.lineTo (c.x + rc * 0.75f * std::sin (ang), c.y - rc * 0.75f * std::cos (ang));
        g.setColour (text); g.strokePath (p, juce::PathStrokeType (size * 0.042f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // a value you drag up and down (the layers' GAIN / TUNE / NUDGE, the bands' ATTACK / SUSTAIN)
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        using namespace mgc;
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
        const bool over = s.isMouseOverOrDragging(), off = ! s.isEnabled();
        const double v = s.getValue(), def = (double) s.getProperties().getWithDefault ("default", 0.0);
        const bool changed = std::abs (v - def) > 1e-6;
        g.setColour (over ? juce::Colour (0xff1c1c1c) : juce::Colour (0xff0e0e0e)); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (over ? line2 : line); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        const juce::String name = s.getProperties()["label"].toString();
        auto inner = r.reduced (5, 0);
        g.setFont (lab (9.5f)); g.setColour (off ? faint.withAlpha (0.5f) : dim);
        const float nw = name.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name) + 4;
        g.drawText (name, inner.removeFromLeft (nw), juce::Justification::centredLeft);
        g.setFont (labSemi (10.5f)); g.setColour (off ? faint.withAlpha (0.5f) : (changed ? acid : text));
        g.drawText (s.getTextFromValue (v), inner, juce::Justification::centredRight);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace mgc;
        const auto kind = b.getProperties()["kind"].toString();
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if (kind == "primary")
        {
            if (on) { g.setColour (acid.withAlpha (0.22f)); g.fillRoundedRectangle (r.expanded (3), 10.0f); }
            g.setColour (on ? (over ? juce::Colour (0xffd8ff5a) : acid) : (over ? juce::Colour (0xff1e1e1e) : panel)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (on ? acid : line2); g.drawRoundedRectangle (r, 8.0f, 1.2f);
        }
        else if (kind == "dashed")
        {
            juce::Path p; p.addRoundedRectangle (r, 8.0f);
            juce::Path d; const float dl[] = { 5.0f, 4.0f }; juce::PathStrokeType (1.0f).createDashedStroke (d, p, dl, 2);
            g.setColour (over ? acid.withAlpha (0.7f) : line2); g.fillPath (d);
        }
        else
        {
            const float rad = kind == "mini" ? 3.0f : (kind == "big" ? 8.0f : 4.0f);
            g.setColour (over ? juce::Colour (0xff1c1c1c) : (kind == "big" ? panel : juce::Colour (0xff0e0e0e))); g.fillRoundedRectangle (r, rad);
            g.setColour (on ? acid : (over ? line2 : line)); g.drawRoundedRectangle (r, rad, 1.0f);
        }
        if (down) { g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (r, 6.0f); }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool) override
    {
        using namespace mgc;
        const auto kind = b.getProperties()["kind"].toString();
        const bool on = b.getToggleState();
        const auto r = b.getLocalBounds().toFloat();
        if (kind == "primary")
        {
            const juce::Colour col = on ? bg : (over ? text : dim);
            // a flask, then the word
            g.setFont (head (20.0f));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), b.getButtonText()) + b.getButtonText().length() * 4.0f;
            const float x0 = r.getCentreX() - (tw + 34) * 0.5f, cy = r.getCentreY();
            juce::Path f;
            f.startNewSubPath (x0 + 6, cy - 11); f.lineTo (x0 + 14, cy - 11);
            f.startNewSubPath (x0 + 7, cy - 11); f.lineTo (x0 + 7, cy - 3); f.lineTo (x0 + 1, cy + 9); f.lineTo (x0 + 20, cy + 9); f.lineTo (x0 + 14, cy - 3); f.lineTo (x0 + 14, cy - 11);
            g.setColour (col); g.strokePath (f, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            g.fillRect (x0 + 3, cy + 4, 15.0f, 5.0f);
            juce::GlyphArrangement ga;
            float x = x0 + 34;
            for (auto ch : b.getButtonText()) { g.drawText (juce::String::charToString (ch), juce::Rectangle<float> (x, r.getY(), 20, r.getHeight()), juce::Justification::centredLeft);
                                                 x += juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), juce::String::charToString (ch)) + 4.0f; }
            return;
        }
        g.setFont (kind == "mini" ? labSemi (11.0f) : lab (12.0f));
        g.setColour (! b.isEnabled() ? faint.withAlpha (0.5f) : (on ? acid : (over ? text : juce::Colour (0xffd8d8d2))));
        g.drawText (b.getButtonText(), r, juce::Justification::centred);
    }

    juce::Font getPopupMenuFont() override { return lab (13.0f); }
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tip (tipText), 340.0f);
        const int w = (int) (tl.getWidth() + 24.0f), h = (int) (tl.getHeight() + 18.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h).constrainedWithin (parentArea);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        const auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tip (t), 340.0f);
        tl.draw (g, r.reduced (12, 9));
    }
private:
    juce::AttributedString tip (const juce::String& t) const
    { juce::AttributedString s; s.append (t, headMed (14.0f), mgc::text); return s; }
    juce::Typeface::Ptr bold, medium, mono, monoSemi;
};
