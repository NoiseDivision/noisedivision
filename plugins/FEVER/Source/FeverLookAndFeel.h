#pragma once
// FEVER's look: "Night Drive". Ultraviolet night, chrome knobs with neon rings, car-radio buttons.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace fvc
{
const juce::Colour bg      { 0xff0a0616 }, bgDeep { 0xff05030b }, panel { 0xff0b0718 }, line { 0xff2c1a4d }, line2 { 0xff3a2a66 },
                   track   { 0xff1d1238 }, cyan { 0xff29e7ff }, pink { 0xffff4fd8 }, violet { 0xff8f5bff }, hot { 0xffff2b8a },
                   text    { 0xfff2ecff }, dim { 0xff8fa6c9 }, soft { 0xffc9b7f2 }, pinkSoft { 0xffff9ad5 };
}

class FeverLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FeverLookAndFeel()
    {
        exo = juce::Typeface::createSystemTypefaceFor (BinaryData::Exo2ExtraBoldItalic_ttf, BinaryData::Exo2ExtraBoldItalic_ttfSize);
        exoSemi = juce::Typeface::createSystemTypefaceFor (BinaryData::Exo2SemiBoldItalic_ttf, BinaryData::Exo2SemiBoldItalic_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
        monoBold = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoBold_ttf, BinaryData::JetBrainsMonoBold_ttfSize);
        using namespace fvc;
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0d0820));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, cyan);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff23164a));
        setColour (juce::PopupMenu::highlightedTextColourId, cyan);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff020106));
        setColour (juce::ComboBox::textColourId, cyan);
        setColour (juce::ComboBox::outlineColourId, line2);
        setColour (juce::ComboBox::arrowColourId, cyan);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf0140c2c));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, pink.withAlpha (0.6f));
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff0d0820));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line2);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff020106));
        setColour (juce::TextEditor::textColourId, cyan);
        setColour (juce::TextEditor::outlineColourId, line2);
        setColour (juce::TextEditor::focusedOutlineColourId, cyan);
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::textColourOffId, soft);
    }

    juce::Font label (float h) const   { return juce::Font (juce::FontOptions (exo).withHeight (h)); }
    juce::Font labelSemi (float h) const { return juce::Font (juce::FontOptions (exoSemi).withHeight (h)); }
    juce::Font value (float h) const   { return juce::Font (juce::FontOptions (mono).withHeight (h)); }
    juce::Font valueBold (float h) const { return juce::Font (juce::FontOptions (monoBold).withHeight (h)); }

    static juce::ColourGradient chrome (juce::Rectangle<float> r)
    {
        juce::ColourGradient g (juce::Colours::white, r.getX(), r.getY(), juce::Colour (0xff2c1a4d), r.getX(), r.getBottom(), false);
        g.addColour (0.40, juce::Colour (0xffa7acd8));
        g.addColour (0.52, juce::Colour (0xff241a40));
        g.addColour (0.66, juce::Colour (0xffff86e2));
        return g;
    }

    // a neon stroke: a few wide, faint passes under the core
    static void neon (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w, float glow = 1.0f)
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (c.withAlpha (0.10f * glow));
            g.strokePath (p, juce::PathStrokeType (w + (float) i * w * 0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        using namespace fvc;
        const bool big = s.getProperties()["big"];
        const juce::String ring = s.getProperties()["ring"].toString();
        const auto box = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float size = std::min (box.getWidth(), box.getHeight());
        const auto c = box.getCentre();
        const float rArc = size * (big ? 0.418f : 0.40f), arcW = size * (big ? 0.050f : 0.05f);
        const float ang = a0 + pos * (a1 - a0);

        if (big)
        {
            g.setColour (bgDeep); g.fillEllipse (juce::Rectangle<float> (size * 0.96f, size * 0.96f).withCentre (c));
            g.setColour (line); g.drawEllipse (juce::Rectangle<float> (size * 0.96f, size * 0.96f).withCentre (c), 1.5f);
        }
        juce::Path tr; tr.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, a0, a1, true);
        if (big)
        {
            juce::Path dashed; const float dl[] = { 2.0f, 6.0f };
            juce::PathStrokeType (arcW).createDashedStroke (dashed, tr, dl, 2);
            g.setColour (track); g.fillPath (dashed);
        }
        else { g.setColour (track); g.strokePath (tr, juce::PathStrokeType (arcW * 0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }

        if (pos > 0.002f)
        {
            juce::Path v; v.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, a0, ang, true);
            if (big)
            {
                // cyan into pink along the arc
                const int steps = 48;
                for (int pass = 0; pass < 2; ++pass)
                    for (int i = 0; i < steps; ++i)
                    {
                        const float t0 = (float) i / steps, t1 = (float) (i + 1) / steps;
                        if (t0 > pos) break;
                        juce::Path seg; seg.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, a0 + t0 * (a1 - a0), a0 + std::min (t1, pos) * (a1 - a0), true);
                        const auto col = cyan.interpolatedWith (pink, t0 / std::max (pos, 0.15f));   // always ends pink
                        if (pass == 0) { g.setColour (col.withAlpha (0.22f)); g.strokePath (seg, juce::PathStrokeType (arcW * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt)); }
                        else { g.setColour (col); g.strokePath (seg, juce::PathStrokeType (arcW * 0.62f, juce::PathStrokeType::curved, i == 0 ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt)); }
                    }
            }
            else neon (g, v, ring == "pink" ? pink : cyan, arcW * 0.9f, 0.8f);
        }

        const float rc = size * (big ? 0.336f : 0.31f), ri = size * (big ? 0.29f : 0.25f);
        const auto chromeR = juce::Rectangle<float> (rc * 2, rc * 2).withCentre (c);
        g.setGradientFill (chrome (chromeR)); g.fillEllipse (chromeR);
        g.setColour (panel); g.fillEllipse (juce::Rectangle<float> (ri * 2, ri * 2).withCentre (c));
        g.setColour (line2); g.drawEllipse (juce::Rectangle<float> (ri * 2, ri * 2).withCentre (c), 1.0f);
        const float pl = ri * (big ? 0.84f : 0.8f);
        juce::Path ptr; ptr.startNewSubPath (c); ptr.lineTo (c.x + pl * std::sin (ang), c.y - pl * std::cos (ang));
        g.setColour (juce::Colours::white);
        g.strokePath (ptr, juce::PathStrokeType (size * (big ? 0.026f : 0.04f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (big)
        {
            g.setFont (value (size * 0.07f)); g.setColour (cyan);
            g.drawText (juce::String (juce::roundToInt (s.getValue())), juce::Rectangle<float> (ri * 2, size * 0.09f).withCentre ({ c.x, c.y + ri * 0.52f }), juce::Justification::centred);
        }
    }

    // the HEAT BAND's two handles (the track is the screen under them)
    int getSliderThumbRadius (juce::Slider& s) override { return s.getSliderStyle() == juce::Slider::TwoValueHorizontal ? 8 : LookAndFeel_V4::getSliderThumbRadius (s); }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::TwoValueHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s); return; }
        using namespace fvc;
        const bool over = s.isMouseOverOrDragging();
        for (float px : { minPos, maxPos })
        {
            const auto r = juce::Rectangle<float> (px - 4.0f, (float) y + 2.0f, 8.0f, (float) h - 4.0f);
            g.setColour (pink.withAlpha (over ? 0.35f : 0.2f)); g.fillRoundedRectangle (r.expanded (3.0f, 1.0f), 5.0f);
            g.setGradientFill (chrome (r)); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (pink); g.drawRoundedRectangle (r, 3.0f, 1.2f);
            g.setColour (bgDeep);
            for (int i = -1; i <= 1; ++i) g.drawHorizontalLine ((int) (r.getCentreY() + (float) i * 4.0f), r.getX() + 2.0f, r.getRight() - 2.0f);
        }
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace fvc;
        const auto kind = b.getProperties()["kind"].toString();
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if (kind == "radio")
        {
            if (on)
            {
                g.setColour (cyan.withAlpha (0.18f)); g.fillRoundedRectangle (r.expanded (4), 9.0f);
                juce::ColourGradient gr (juce::Colour (0xff1d3d66), 0, r.getY(), juce::Colour (0xff0b1430), 0, r.getBottom(), false);
                g.setGradientFill (gr); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (cyan); g.drawRoundedRectangle (r, 6.0f, 1.2f);
            }
            else
            {
                juce::ColourGradient gr (juce::Colour (over ? 0xff352a5a : 0xff2a2148), 0, r.getY(), juce::Colour (0xff110b22), 0, r.getBottom(), false);
                g.setGradientFill (gr); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (juce::Colour (0xff4a3a7a)); g.drawRoundedRectangle (r, 6.0f, 1.0f);
                g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawHorizontalLine ((int) r.getY() + 2, r.getX() + 6, r.getRight() - 6);
            }
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (r, 6.0f); }
        }
        else if (kind == "led" || kind == "switch") {}
        else   // small header buttons
        {
            g.setColour (over ? juce::Colour (0xff140d2a) : panel); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? cyan : line2); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool) override
    {
        using namespace fvc;
        const auto kind = b.getProperties()["kind"].toString();
        const bool on = b.getToggleState();
        auto r = b.getLocalBounds().toFloat();
        if (kind == "radio")
        {
            const auto num = b.getProperties()["num"].toString();
            auto inner = r.reduced (14, 0);
            g.setFont (value (12.0f)); g.setColour (on ? cyan : dim);
            g.drawText (num, inner.removeFromLeft (14), juce::Justification::centredLeft);
            inner.removeFromLeft (8);
            g.setFont (label (17.0f)); g.setColour (on ? juce::Colours::white : juce::Colour (0xffd9d2f2));
            g.drawText (b.getButtonText(), inner, juce::Justification::centredLeft);
        }
        else if (kind == "led")
        {
            const auto col = b.getProperties()["ring"].toString() == "pink" ? pink : cyan;
            auto dot = juce::Rectangle<float> (7, 7).withCentre ({ r.getCentreX() - g.getCurrentFont().getHeight(), r.getCentreY() });
            g.setFont (label (11.0f));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), b.getButtonText());
            const float total = 7 + 6 + tw, x0 = r.getCentreX() - total * 0.5f;
            dot = juce::Rectangle<float> (x0, r.getCentreY() - 3.5f, 7, 7);
            if (on) { g.setColour (col.withAlpha (0.35f)); g.fillEllipse (dot.expanded (3)); }
            g.setColour (on ? col : line2); g.fillEllipse (dot);
            g.setColour (on ? col : (over ? soft : juce::Colour (0xff6a5a8f)));
            g.drawText (b.getButtonText(), juce::Rectangle<float> (x0 + 13, r.getY(), tw + 4, r.getHeight()), juce::Justification::centredLeft);
        }
        else if (kind == "switch")
        {
            auto sw = juce::Rectangle<float> (46, 24).withCentre ({ r.getX() + 23, r.getCentreY() });
            if (on) { g.setColour (hot.withAlpha (0.3f)); g.fillRoundedRectangle (sw.expanded (5), 17.0f); }
            g.setColour (on ? hot : juce::Colour (0xff24163f)); g.fillRoundedRectangle (sw, 12.0f);
            g.setColour (on ? hot : line2); g.drawRoundedRectangle (sw, 12.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.55f));
            g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre ({ on ? sw.getRight() - 12 : sw.getX() + 12, sw.getCentreY() }));
            g.setFont (label (16.0f)); g.setColour (on ? pink : (over ? pinkSoft : pink.withAlpha (0.6f)));
            g.drawText (b.getButtonText(), r.withTrimmedLeft (58), juce::Justification::centredLeft);
        }
        else
        {
            g.setFont (kind == "mini" ? label (11.0f) : label (12.0f));
            g.setColour (on ? cyan : (over ? text : soft));
            g.drawText (b.getButtonText(), r, juce::Justification::centred);
        }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (juce::Colour (0xff020106)); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (fvc::line2); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return value (13.0f); }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds (10, 0, b.getWidth() - 16, b.getHeight());
        l.setFont (value (13.0f));
    }
    juce::Font getPopupMenuFont() override { return value (13.0f); }
    juce::Font getAlertWindowTitleFont() override { return label (18.0f); }
    juce::Font getAlertWindowMessageFont() override { return labelSemi (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return label (12.0f); }
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tooltipText (tipText), 340.0f);
        const int w = (int) (tl.getWidth() + 24.0f), h = (int) (tl.getHeight() + 18.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h).constrainedWithin (parentArea);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        const auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tooltipText (t), 340.0f);
        tl.draw (g, r.reduced (12, 9));
    }

private:
    juce::AttributedString tooltipText (const juce::String& t) const
    {
        juce::AttributedString s; s.setJustification (juce::Justification::topLeft);
        s.append (t, labelSemi (14.0f), fvc::text);
        return s;
    }
    juce::Typeface::Ptr exo, exoSemi, mono, monoBold;
};
