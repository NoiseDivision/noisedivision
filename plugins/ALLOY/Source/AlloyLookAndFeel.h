#pragma once
// ALLOY's look: a vintage rack unit. Dark anodised, brushed aluminium; every word engraved into the
// metal; fluted black knobs with machined brass caps; raised buttons with their lettering pressed in.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace alc
{
const juce::Colour ink { 0xffd8cdbc }, amber { 0xffffb547 }, amberHot { 0xffffc27a }, orange { 0xffff6a1a },
                   white { 0xfffff1e2 }, crt { 0xff130904 }, dark { 0xff0a0807 };
inline juce::Image img (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
}

class AlloyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AlloyLookAndFeel()
    {
        semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
        bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
        vfd = juce::Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf, BinaryData::VT323Regular_ttfSize);
        knob = alc::img (BinaryData::knob2_png, BinaryData::knob2_pngSize);
        pointer = alc::img (BinaryData::pointer2_png, BinaryData::pointer2_pngSize);
        lampOn = alc::img (BinaryData::lamp_on_png, BinaryData::lamp_on_pngSize);
        lampOff = alc::img (BinaryData::lamp_off_png, BinaryData::lamp_off_pngSize);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1a1512));
        setColour (juce::PopupMenu::textColourId, alc::ink);
        setColour (juce::PopupMenu::headerTextColourId, alc::amber);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a2a1c));
        setColour (juce::PopupMenu::highlightedTextColourId, alc::amberHot);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf01a1512));
        setColour (juce::TooltipWindow::textColourId, alc::ink);
        setColour (juce::TooltipWindow::outlineColourId, alc::amber.withAlpha (0.5f));
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff1a1512));
        setColour (juce::AlertWindow::textColourId, alc::ink);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0a0604));
        setColour (juce::TextEditor::textColourId, alc::amber);
        setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff4a3f37));
        setColour (juce::TextEditor::focusedOutlineColourId, alc::amber);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a231e));
        setColour (juce::TextButton::textColourOffId, alc::ink);
    }

    juce::Font label (float h) const { return juce::Font (juce::FontOptions (semi).withHeight (h)); }
    juce::Font labelBold (float h) const { return juce::Font (juce::FontOptions (bold).withHeight (h)); }
    juce::Font display (float h) const { return juce::Font (juce::FontOptions (vfd).withHeight (h)); }

    // text engraved into the plate: cut through the dark finish to bright metal, the top wall in shadow
    static void engraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                          juce::Justification j = juce::Justification::centred, float tracking = 0.12f)
    {
        auto ft = f.withExtraKerningFactor (tracking);
        g.setFont (ft);
        g.setColour (juce::Colours::black.withAlpha (0.9f)); g.drawText (t, r.translated (0, -1.0f), j, false);
        g.setColour (juce::Colour (0x24ffebd2)); g.drawText (t, r.translated (0, 1.0f), j, false);
        juce::ColourGradient metal (juce::Colour (0xff7e766c), 0, r.getCentreY() - ft.getHeight() * 0.5f,
                                    juce::Colour (0xffe8e1d6), 0, r.getCentreY() + ft.getHeight() * 0.5f, false);
        metal.addColour (0.45, juce::Colour (0xffd9d1c5)); metal.addColour (0.7, juce::Colour (0xffb4ac9f));
        g.setGradientFill (metal); g.drawText (t, r, j, false);
    }
    // lettering pressed into a button: light, with its top edge in shadow
    static void pressed (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f, bool lit)
    {
        g.setFont (f.withExtraKerningFactor (0.1f));
        g.setColour (juce::Colours::black.withAlpha (0.9f)); g.drawText (t, r.translated (0, -1.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0x29ffebd2)); g.drawText (t, r.translated (0, 1.0f), juce::Justification::centred, false);
        g.setColour (lit ? juce::Colour (0xfff2e4cc) : alc::ink); g.drawText (t, r, juce::Justification::centred, false);
    }
    // a raised button face
    static void bevel (juce::Graphics& g, juce::Rectangle<float> r, float rad, bool over, bool down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (r.translated (0, 2).expanded (0.5f), rad + 1);
        g.setColour (juce::Colour (0xff0a0807)); g.fillRoundedRectangle (r.expanded (1), rad + 1);
        juce::ColourGradient grad (juce::Colour (down ? 0xff1d1814 : (over ? 0xff443a33 : 0xff3b332d)), 0, r.getY(),
                                   juce::Colour (down ? 0xff2a231e : 0xff181310), 0, r.getBottom(), false);
        grad.addColour (0.55, juce::Colour (down ? 0xff221c18 : 0xff231d19));
        g.setGradientFill (grad); g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colour (down ? 0x10ffebd2 : 0x29ffebd2)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + rad, r.getRight() - rad);
    }
    // a sunken well in the plate
    static void well (juce::Graphics& g, juce::Rectangle<float> r, float rad, float shade = 0.16f)
    {
        g.setColour (juce::Colours::black.withAlpha (shade)); g.fillRoundedRectangle (r, rad);
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.13f * (1.0f - i / 6.0f)));
            g.drawRoundedRectangle (r.reduced ((float) i * 0.5f).translated (0, (float) i * 0.5f), rad, 1.0f);
        }
        g.setColour (juce::Colour (0x0dffebd2)); g.drawHorizontalLine ((int) r.getBottom(), r.getX() + rad, r.getRight() - rad);
    }

    // knobs: the rendered knob, the pointer turned, the scale engraved around it (with step names for stepped knobs)
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto box = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float size = std::min (box.getWidth(), box.getHeight());
        const auto c = box.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const auto steps = juce::StringArray::fromTokens (s.getProperties()["steps"].toString(), "|", "");
        const int nt = steps.size() > 1 ? steps.size() : 11;
        const float rt0 = size * 0.44f, rt1 = size * 0.49f;
        for (int i = 0; i < nt; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) (nt - 1);
            const juce::Line<float> ln (c.x + rt0 * std::sin (a), c.y - rt0 * std::cos (a), c.x + rt1 * std::sin (a), c.y - rt1 * std::cos (a));
            g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawLine (ln.getStartX(), ln.getStartY() - 1, ln.getEndX(), ln.getEndY() - 1, 1.6f);
            g.setColour (juce::Colour (0xffcfc6b8)); g.drawLine (ln, 1.4f);
        }
        const float ks = size * 0.84f;
        const auto kr = juce::Rectangle<float> (ks, ks).withCentre (c);
        g.setOpacity (1.0f);
        g.drawImage (knob, kr, juce::RectanglePlacement::stretchToFit);
        g.drawImageTransformed (pointer, juce::AffineTransform::scale (ks / (float) pointer.getWidth())
                                             .translated (-ks * 0.5f, -ks * 0.5f).rotated (ang).translated (c.x, c.y));
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        bevel (g, r, b.getProperties()["round"] ? r.getHeight() * 0.5f : 4.0f, over, down);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        const bool lamp = b.getProperties()["lamp"];
        const float fh = (float) b.getProperties().getWithDefault ("fh", 15.0);
        if (lamp)
        {
            const float ls = juce::jmin (16.0f, r.getHeight() - 8.0f);
            const auto lr = juce::Rectangle<float> (r.getX() + 7, r.getCentreY() - ls * 0.5f, ls, ls);
            g.setOpacity (1.0f); g.drawImage (b.getToggleState() ? lampOn : lampOff, lr);
            r.removeFromLeft (ls + 6);
        }
        if (! b.isEnabled()) g.setOpacity (0.4f);
        pressed (g, b.getButtonText(), r, labelBold (fh), b.getToggleState());
    }
    juce::Font getPopupMenuFont() override { return label (18.0f); }
    juce::Font getAlertWindowMessageFont() override { return label (18.0f); }
    juce::Font getAlertWindowTitleFont() override { return labelBold (20.0f); }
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
    juce::AttributedString tip (const juce::String& t) const { juce::AttributedString s; s.append (t, label (17.0f), alc::ink); return s; }
    juce::Typeface::Ptr semi, bold, vfd;
    juce::Image knob, pointer, lampOn, lampOff;
};
